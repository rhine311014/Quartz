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
    int k = 0;  // 20261031 ZJH 写入第几个角
    // 20261031 ZJH 沿主轴取两端（负、正半长）
    for (int a : {-1, 1}) {
        // 20261031 ZJH 沿法向取两侧（负、正半宽）
        for (int n : {-1, 1}) {
            pRows[k] = b.dRow + a * b.dLen1 * (-dS) + n * b.dLen2 * dC;  // 20261031 ZJH 角的行：中心 + 主轴分量 + 法向分量
            pCols[k] = b.dCol + a * b.dLen1 * dC + n * b.dLen2 * dS;     // 20261031 ZJH 角的列：同上
            ++k;  // 20261031 ZJH 移到下一个角的槽位
        }
    }
}

// 20261027 ZJH 一维：覆盖 [v0, v1)、长度补到 16 的倍数、放进 [0, nSize)；交回起点与长度（长度 0 = 放不下）
void fitAxis(double dV0, double dV1, int nSize, int* pStart, int* pLen) {
    const int nFloor16 = (nSize / 16) * 16;              // 20261027 ZJH 图里放得下的最大 16 倍数
    int n0 = static_cast<int>(std::floor(dV0));          // 20261031 ZJH 起点向下取整
    int n1 = static_cast<int>(std::ceil(dV1));           // 20261031 ZJH 终点向上取整，保证罩住
    n0 = std::clamp(n0, 0, nSize);                       // 20261031 ZJH 起点夹进图内
    n1 = std::clamp(n1, 0, nSize);                        // 20261031 ZJH 终点夹进图内
    int nLen = std::max(16, ((n1 - n0 + 15) / 16) * 16);  // 20261027 ZJH 补到 16 的倍数
    nLen = std::min(nLen, nFloor16);                      // 20261027 ZJH 不超过图
    int nStart = n0 - (nLen - (n1 - n0)) / 2;             // 20261027 ZJH 居中扩
    nStart = std::clamp(nStart, 0, std::max(0, nSize - nLen));  // 20261031 ZJH 扩出图外就贴着图边放
    *pStart = nStart;  // 20261031 ZJH 交回起点
    *pLen = nLen;      // 20261031 ZJH 交回长度
}

}   // namespace

// 20261031 ZJH 两个框的外接区域外扩 nPad、宽高补到 16 的倍数，作为推理区域。图太小或区域超上限交回假并写原因
bool aiEdgeCropRect(const AiEdgeBox& a, const AiEdgeBox& b, int nImageW, int nImageH, int nPad, int nMaxSide, int* pRow0, int* pCol0, int* pW, int* pH, QString* pWhy) {
    // 20261031 ZJH 图连 16 × 16 都不到：模型跑不了
    if (nImageW < 16 || nImageH < 16) {
        // 20261031 ZJH 原因带上图幅
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "图太小（%1 × %2）：AI 边缘要至少 16 × 16").arg(nImageW).arg(nImageH);
        return false;          // 20261031 ZJH 推理区域取不出
    }
    double arrR[8], arrC[8];   // 20261027 ZJH 两个框的八个角
    boxCorners(a, arrR, arrC);  // 20261031 ZJH 框 A 的四个角放前四格
    boxCorners(b, arrR + 4, arrC + 4);  // 20261031 ZJH 框 B 的四个角放后四格
    // 20261031 ZJH 八个角的行范围，两头各外扩 nPad
    const double dR0 = *std::min_element(arrR, arrR + 8) - nPad, dR1 = *std::max_element(arrR, arrR + 8) + nPad;
    // 20261031 ZJH 八个角的列范围，两头各外扩 nPad
    const double dC0 = *std::min_element(arrC, arrC + 8) - nPad, dC1 = *std::max_element(arrC, arrC + 8) + nPad;
    int nRow0 = 0, nH = 0, nCol0 = 0, nW = 0;  // 20261031 ZJH 推理区域的起点与宽高
    fitAxis(dR0, dR1, nImageH, &nRow0, &nH);   // 20261031 ZJH 行向：补到 16 的倍数并放进图内
    fitAxis(dC0, dC1, nImageW, &nCol0, &nW);   // 20261031 ZJH 列向：同上
    // 20261031 ZJH 任一边超过上限：拒绝，提示把框缩小、靠近顶点
    if (nW > nMaxSide || nH > nMaxSide) {
        // 20261031 ZJH 原因带上区域大小与上限
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "两个搜索框罩住的区域太大（%1 × %2，上限 %3）：把框缩小、靠近顶点").arg(nW).arg(nH).arg(nMaxSide);
        return false;  // 20261031 ZJH 推理区域取不出
    }
    *pRow0 = nRow0;    // 20261031 ZJH 交回区域左上角行
    *pCol0 = nCol0;    // 20261031 ZJH 交回区域左上角列
    *pW = nW;          // 20261031 ZJH 交回区域宽
    *pH = nH;          // 20261031 ZJH 交回区域高
    return true;       // 20261031 ZJH 推理区域取好了
}

// 20261031 ZJH 在一个框里用置信边像素拟一条直线：细化、去小碎段、按主轴排序、Tukey 拟合。点不够交回 bOk 假
AiEdgeLine aiEdgeFitLine(const HalconCpp::HRegion& hoEdges, const AiEdgeBox& box, int nMinPoints) {
    using namespace HalconCpp;  // 20261031 ZJH 函数内直接用 HALCON 的类名
    AiEdgeLine line;   // 20261027 ZJH 交回
    try {              // 20261031 ZJH HALCON 出错按没拟合出来处理
        HRegion hoBox;          // 20261031 ZJH 框本身的区域
        hoBox.GenRectangle2(box.dRow, box.dCol, box.dPhi, box.dLen1, box.dLen2);   // 20261027 ZJH 这个框
        const HRegion hoSkel = hoEdges.Intersection(hoBox).Skeleton();             // 20261027 ZJH 框里的边、细化成一像素宽
        // 20261027 ZJH A2 评审重要 6：只留大段（≥ 最大一段的 1/4）——框里的小碎边（污点、毛刺、反光点）不进拟合；断成几截的同一条边都留着
        const HRegion hoParts = hoSkel.Connection();
        HTuple htPartRow, htPartCol;  // 20261031 ZJH 各段重心的行列（接口要的出参，这里用不上）
        const HTuple htArea = hoParts.AreaCenter(&htPartRow, &htPartCol);  // 20261031 ZJH 各段的像素数
        HRegion hoIn = hoSkel;        // 20261031 ZJH 进拟合的边像素，缺省整片
        // 20261031 ZJH 断成不止一段时才筛
        if (htArea.Length() > 1) {
            const double dMaxArea = htArea.TupleMax().D();                 // 20261031 ZJH 最大一段的像素数
            // 20261031 ZJH 只留不小于最大段 1/4 的段，再并成一个区域
            hoIn = hoParts.SelectShape("area", "and", std::max(1.0, 0.25 * dMaxArea), 1e12).Union1();
        }
        HTuple htRows, htCols;  // 20261031 ZJH 边像素的行列
        hoIn.GetRegionPoints(&htRows, &htCols);  // 20261031 ZJH 取出全部边像素
        const Hlong nN = htRows.Length();        // 20261031 ZJH 边像素个数
        // 20261031 ZJH 点数不够拟合
        if (nN < nMinPoints) {
            line.nPoints = static_cast<int>(nN);  // 20261031 ZJH 记下实际找到的边像素数，bOk 仍为假
            return line;   // 20261027 ZJH 点太少：没拟合出来
        }
        // 20261027 ZJH 按框的主轴方向投影排序（轮廓要有序；投影的最小 / 最大就是线段两端）
        const double dDr = -std::sin(box.dPhi), dDc = std::cos(box.dPhi);
        std::vector<std::pair<double, Hlong>> vec;  // 20261031 ZJH （投影坐标, 原下标）对
        vec.reserve(static_cast<std::size_t>(nN));  // 20261031 ZJH 预留全部点
        // 20261031 ZJH 每个点投到主轴上，记下投影与它在元组里的下标
        for (Hlong i = 0; i < nN; ++i) vec.emplace_back((htRows[i].D() - box.dRow) * dDr + (htCols[i].D() - box.dCol) * dDc, i);
        std::sort(vec.begin(), vec.end());          // 20261031 ZJH 按投影从小到大排
        HTuple htR, htC;  // 20261031 ZJH 排好序的行列
        // 20261031 ZJH 按排序后的次序取回行列
        for (const auto& pr : vec) {
            htR.Append(htRows[pr.second]);          // 20261031 ZJH 行
            htC.Append(htCols[pr.second]);          // 20261031 ZJH 列
        }
        HXLDCont hoCont;  // 20261031 ZJH 有序点连成的轮廓
        hoCont.GenContourPolygonXld(htR, htC);      // 20261031 ZJH 按排序后的点生成多边形轮廓
        HTuple htRb, htCb, htRe, htCe, htNr, htNc, htDist;  // 20261031 ZJH 拟合线的起点、终点、法向与距离
        // 20261031 ZJH Tukey 稳健拟合直线：全部点参与、不裁端点、迭代 5 次、剔外点系数 2.0
        hoCont.FitLineContourXld("tukey", -1, 0, 5, 2.0, &htRb, &htCb, &htRe, &htCe, &htNr, &htNc, &htDist);
        if (htRb.Length() < 1) return line;                 // 20261031 ZJH 拟合不出：交回没拟合出来
        line.dR1 = htRb[0].D();  // 20261031 ZJH 线段起点行
        line.dC1 = htCb[0].D();  // 20261031 ZJH 线段起点列
        line.dR2 = htRe[0].D();  // 20261031 ZJH 线段终点行
        line.dC2 = htCe[0].D();  // 20261031 ZJH 线段终点列
        line.nPoints = static_cast<int>(nN);  // 20261031 ZJH 参与拟合的点数
        // 20261031 ZJH 四个端点都是有限数且线段长度不为零，才算拟合成功
        line.bOk = std::isfinite(line.dR1) && std::isfinite(line.dC1) && std::isfinite(line.dR2) && std::isfinite(line.dC2)
                   && std::hypot(line.dR2 - line.dR1, line.dC2 - line.dC1) > 1e-6;
    } catch (const HException&) {             // 20261031 ZJH HALCON 出错
        line.bOk = false;   // 20261027 ZJH 拟合不出：按没拟合出来
    }
    return line;            // 20261031 ZJH 交回拟合结果
}

// 20261031 ZJH 亚像素精修：沿粗线均匀取剖面，各取最强的灰度跳变，再拟一次直线。精修不成交回 bOk 假，调用方退回粗线
AiEdgeLine aiEdgeRefineLine(const HalconCpp::HImage& hoGray, const AiEdgeLine& coarse, double dBand, double dWidth, double dSigma, int nSamples,
                            int nMinPoints, const QString& strInterpolation) {
    using namespace HalconCpp;  // 20261031 ZJH 函数内直接用 HALCON 的类名
    AiEdgeLine line;   // 20261027 ZJH 交回
    if (!coarse.bOk || nSamples < 1) return line;  // 20261031 ZJH 没有粗线或不取剖面：精修不成
    const double dDr = coarse.dR2 - coarse.dR1, dDc = coarse.dC2 - coarse.dC1;   // 20261027 ZJH 粗线方向
    if (!(std::hypot(dDr, dDc) > 1.0)) return line;  // 20261031 ZJH 粗线短于 1 px：方向不可靠，不精修
    // 20261027 ZJH 剖面方向 = 线的法向。HMeasure 的扫描方向是 (−sinφ, cosφ)：线自己的 φ = atan2(−Δ行, Δ列)，转 90° 是法向
    const double dPhiProfile = std::atan2(-dDr, dDc) + 1.57079632679489661923;
    try {  // 20261031 ZJH HALCON 出错按精修不成处理
        Hlong nW = 0, nH = 0;  // 20261031 ZJH 图幅，建量测句柄要用
        hoGray.GetImageSize(&nW, &nH);  // 20261031 ZJH 取图幅
        const std::string strInterp = strInterpolation.toStdString();  // 20261031 ZJH 插值方式名，转成 HALCON 要的窄字符串
        HTuple htR, htC;   // 20261027 ZJH 各剖面上最强的那条边
        // 20261031 ZJH 逐个剖面，共 nSamples 个
        for (int k = 0; k < nSamples; ++k) {
            const double t = (k + 0.5) / nSamples;   // 20261027 ZJH 沿粗线均匀取（不贴两端）
            try {          // 20261031 ZJH 单个剖面出错只跳过它
                // 20261031 ZJH 在粗线第 k 个取样点上建一个垂直于线的量测矩形
                HMeasure m(coarse.dR1 + t * dDr, coarse.dC1 + t * dDc, dPhiProfile, dBand, dWidth, nW, nH, strInterp.c_str());
                HTuple htEr, htEc, htAmp, htDist;    // 20261031 ZJH 边点行、列、幅值与间距
                // 20261031 ZJH 沿剖面找全部灰度跳变：阈值 1、两种极性都收
                m.MeasurePos(hoGray, dSigma, 1.0, "all", "all", &htEr, &htEc, &htAmp, &htDist);
                if (htAmp.Length() == 0) continue;   // 20261027 ZJH 这个剖面没有跳变
                Hlong nPick = 0;   // 20261027 ZJH 最强（并列留先出现的，同卡尺的约定）
                // 20261031 ZJH 从第二个起逐个比幅值的绝对值
                for (Hlong j = 1; j < htAmp.Length(); ++j) {
                    if (std::abs(htAmp[j].D()) > std::abs(htAmp[nPick].D())) nPick = j;  // 20261031 ZJH 更强才换（并列不换）
                }
                htR.Append(htEr[nPick]);  // 20261031 ZJH 收这个剖面最强边点的行
                htC.Append(htEc[nPick]);  // 20261031 ZJH 收列
            } catch (const HException&) {  // 20261031 ZJH 这一个剖面出错
                continue;   // 20261027 ZJH 剖面落到图外等：跳过这一个
            }
        }
        if (htR.Length() < nMinPoints) return line;   // 20261027 ZJH 有边的剖面太少：精修不成
        HXLDCont hoCont;  // 20261031 ZJH 剖面边点连成的轮廓
        hoCont.GenContourPolygonXld(htR, htC);   // 20261027 ZJH 剖面本来就沿线有序
        HTuple htRb, htCb, htRe, htCe, htNr, htNc, htDist;  // 20261031 ZJH 拟合线的起点、终点、法向与距离
        // 20261031 ZJH Tukey 稳健拟合直线，参数与粗线那次相同
        hoCont.FitLineContourXld("tukey", -1, 0, 5, 2.0, &htRb, &htCb, &htRe, &htCe, &htNr, &htNc, &htDist);
        if (htRb.Length() < 1) return line;                 // 20261031 ZJH 拟合不出：精修不成
        line.dR1 = htRb[0].D();  // 20261031 ZJH 线段起点行
        line.dC1 = htCb[0].D();  // 20261031 ZJH 线段起点列
        line.dR2 = htRe[0].D();  // 20261031 ZJH 线段终点行
        line.dC2 = htCe[0].D();  // 20261031 ZJH 线段终点列
        line.nPoints = static_cast<int>(htR.Length());  // 20261031 ZJH 参与拟合的剖面数
        // 20261031 ZJH 四个端点都是有限数且线段长度不为零，才算精修成功
        line.bOk = std::isfinite(line.dR1) && std::isfinite(line.dC1) && std::isfinite(line.dR2) && std::isfinite(line.dC2)
                   && std::hypot(line.dR2 - line.dR1, line.dC2 - line.dC1) > 1e-6;
    } catch (const HException&) {                       // 20261031 ZJH HALCON 出错
        line.bOk = false;   // 20261027 ZJH 精修不成：调用方用粗线
    }
    return line;            // 20261031 ZJH 交回精修结果
}

// 20261031 ZJH 按设备与推理尺寸备好边缘模型：没读过或换了设备就重读，尺寸变了只重设尺寸。失败交回假并写原因
bool AiEdgeExtractor::ensure(const QString& strDevice, int nW, int nH, QString* pWhy) {
    using namespace HalconCpp;  // 20261031 ZJH 函数内直接用 HALCON 的类名
    if (m_hvModel.Length() > 0 && strDevice == m_strDevice && nW == m_nW && nH == m_nH) return true;   // 20261027 ZJH 都没变
    try {                       // 20261031 ZJH 读模型、设参数的 HALCON 异常统一接住
        if (m_hvModel.Length() == 0 || strDevice != m_strDevice) {   // 20261027 ZJH 没读过 / 换设备：重读
            // 20261031 ZJH 模型文件：HALCON 安装目录下自带的边缘模型
            const QString strPath = abi::expandEnv(QStringLiteral("${HALCONROOT}/dl/pretrained_dl_edge_extractor.hdl"));
            // 20261031 ZJH 文件不在：多半是 HALCON 没装全
            if (!QFileInfo::exists(strPath)) {
                // 20261031 ZJH 原因点名找不到的路径
                if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "找不到 HALCON 自带的边缘模型 %1（HALCON 26.05 装全了没有？）").arg(strPath);
                return false;  // 20261031 ZJH 模型读不了
            }
            HTuple hvDevice;   // 20261027 ZJH 设备
            HTuple hvGpus;     // 20261031 ZJH 本机可用的 GPU 设备
            QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);  // 20261031 ZJH 查 GPU 设备
            const bool bGpu = strDevice == QLatin1String("gpu") || (strDevice != QLatin1String("cpu") && hvGpus.Length() > 0);   // 20261027 ZJH 自动：有 GPU 用 GPU
            // 20261031 ZJH 明确选了 GPU 而本机没有：报错
            if (bGpu && hvGpus.Length() == 0) {
                // 20261031 ZJH 原因说清没有可用的 GPU
                if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "选了 GPU，但本机没有可用的 GPU");
                return false;  // 20261031 ZJH 设备不可用
            }
            // 20261031 ZJH 用 GPU：取第一块
            if (bGpu) {
                hvDevice = hvGpus[0];  // 20261031 ZJH 第一块 GPU
            } else {                   // 20261031 ZJH 用 CPU
                HTuple hvCpus;         // 20261031 ZJH 本机可用的 CPU 设备
                QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);  // 20261031 ZJH 查 CPU 设备
                // 20261031 ZJH 连 CPU 设备都没有：深度学习运行时有问题
                if (hvCpus.Length() == 0) {
                    // 20261031 ZJH 原因说清认不到 CPU 设备
                    if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "本机的深度学习运行时认不到 CPU 设备");
                    return false;  // 20261031 ZJH 设备不可用
                }
                hvDevice = hvCpus[0];  // 20261031 ZJH 第一个 CPU 设备
            }
            HTuple hvModel;            // 20261031 ZJH 新读的模型句柄
            ReadDlModel(HTuple(strPath.toUtf8().constData()), &hvModel);  // 20261031 ZJH 读模型文件（路径按 UTF-8）
            SetDlModelParam(hvModel, HTuple("batch_size"), HTuple(1));    // 20261031 ZJH 一次推理一张
            bool bOnGpu = bGpu;   // 20261027 ZJH 实际用上的是不是 GPU
            try {                 // 20261031 ZJH 设设备单独接异常：自动档可退回 CPU
                SetDlModelParam(hvModel, HTuple("device"), hvDevice);     // 20261031 ZJH 把模型放到选定的设备上
            } catch (const HException&) {  // 20261031 ZJH 设备设不上
                // 20261027 ZJH 评审次要 9：自动选了 GPU 但用不了（驱动 / 显存 / 运行时不对）——退回 CPU；明确选了 GPU 的照报错
                if (!bGpu || strDevice == QLatin1String("gpu")) throw;
                HTuple hvCpus;  // 20261031 ZJH 退回用的 CPU 设备
                QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);  // 20261031 ZJH 查 CPU 设备
                if (hvCpus.Length() == 0) throw;  // 20261031 ZJH 连 CPU 都没有：照原异常报
                hvDevice = hvCpus[0];             // 20261031 ZJH 改用第一个 CPU 设备
                SetDlModelParam(hvModel, HTuple("device"), hvDevice);                // 20261031 ZJH 模型改放到 CPU 上
                bOnGpu = false;                   // 20261031 ZJH 记下实际用的是 CPU
            }
            HTuple htMin, htMax, htName;          // 20261031 ZJH 模型的灰度范围与设备名
            GetDlModelParam(hvModel, HTuple("image_range_min"), &htMin);  // 20261031 ZJH 模型要的输入灰度下限
            GetDlModelParam(hvModel, HTuple("image_range_max"), &htMax);  // 20261031 ZJH 模型要的输入灰度上限
            GetDlDeviceParam(hvDevice, HTuple("name"), &htName);          // 20261031 ZJH 设备名，写进设备说明
            m_dRangeMin = htMin.D();  // 20261031 ZJH 缓存灰度下限
            m_dRangeMax = htMax.D();  // 20261031 ZJH 缓存灰度上限
            // 20261031 ZJH 设备说明：GPU 或 CPU 加上设备名
            m_strDeviceText = (bOnGpu ? QStringLiteral("GPU: ") : QStringLiteral("CPU: ")) + QString::fromUtf8(htName.S().Text());
            m_hvModel = hvModel;      // 20261031 ZJH 缓存模型句柄
            m_strDevice = strDevice;  // 20261031 ZJH 缓存设备选项
            m_nW = 0;                 // 20261031 ZJH 尺寸作废，下面重设
            m_nH = 0;                 // 20261031 ZJH 同上
        }
        HTuple htDims;   // 20261027 ZJH 推理尺寸 [宽, 高, 1]（被 16 整除）
        htDims.Append(static_cast<Hlong>(nW));  // 20261031 ZJH 宽
        htDims.Append(static_cast<Hlong>(nH));  // 20261031 ZJH 高
        htDims.Append(1);                       // 20261031 ZJH 单通道
        SetDlModelParam(m_hvModel, HTuple("image_dimensions"), htDims);  // 20261031 ZJH 设推理尺寸
        m_nW = nW;  // 20261031 ZJH 缓存推理宽
        m_nH = nH;  // 20261031 ZJH 缓存推理高
        return true;  // 20261031 ZJH 模型就绪
    } catch (const HException& e) {  // 20261031 ZJH 读模型或设参数出错
        m_hvModel = HTuple();  // 20261031 ZJH 清掉模型句柄，下次重读
        // 20261031 ZJH 原因带上 HALCON 原文与算子名
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "边缘模型载入失败：%1").arg(halconText(e));
        return false;          // 20261031 ZJH 模型不可用
    }
}

// 20261031 ZJH 在推理区域上跑边缘模型，交回整图坐标里置信的边区域。失败交回假并写原因
bool AiEdgeExtractor::extract(const HalconCpp::HImage& hoImage, int nRow0, int nCol0, int nW, int nH, double dMinConfidence, const QString& strDevice,
                              HalconCpp::HRegion* pEdges, QString* pWhy) {
    using namespace HalconCpp;  // 20261031 ZJH 函数内直接用 HALCON 的类名
    if (!ensure(strDevice, nW, nH, pWhy)) return false;           // 20261031 ZJH 备好模型，备不好时原因已写
    try {                       // 20261031 ZJH 推理过程的 HALCON 异常统一接住
        HImage hoCrop = hoImage.CropPart(nRow0, nCol0, nW, nH);   // 20261027 ZJH 推理区域
        if (hoCrop.CountChannels().I() >= 3) hoCrop = hoCrop.Rgb1ToGray();   // 20261027 ZJH 模型只收单通道
        else if (hoCrop.CountChannels().I() == 2) hoCrop = hoCrop.AccessChannel(1);  // 20261031 ZJH 两通道：取第一个通道
        // 20261027 ZJH 预处理（同 preprocess_dl_samples 的 'none'）：转实数、0–255 线性映射到模型的灰度范围
        const bool bByte = QString::fromUtf8(hoCrop.GetImageType().S().Text()) == QLatin1String("byte");
        HImage hoReal = hoCrop.ConvertImageType("real");  // 20261031 ZJH 转实数图
        // 20261031 ZJH 不是 8 位图：先拉到 0–255
        if (!bByte) {
            // 20261027 ZJH 评审次要 10：uint2（10 / 12 位）等不是 0–255 的：先按这块区域的最小 / 最大拉到 0–255（不然映射完全饱和）
            double dMin = 0.0, dMax = 0.0, dRange = 0.0;
            hoReal.MinMaxGray(hoReal.GetDomain(), 0.0, &dMin, &dMax, &dRange);  // 20261031 ZJH 取这块区域的最小、最大灰度（不剔百分比）
            const double dSpan = dMax - dMin;  // 20261031 ZJH 灰度跨度
            // 20261031 ZJH 跨度为正才线性拉伸到 0–255，整块一个灰度就不动
            if (dSpan > 0.0) hoReal = hoReal.ScaleImage(255.0 / dSpan, -dMin * 255.0 / dSpan);
        }
        hoReal = hoReal.ScaleImage((m_dRangeMax - m_dRangeMin) / 255.0, m_dRangeMin);  // 20261031 ZJH 0–255 线性映射到模型要的灰度范围
        HTuple hvSample;  // 20261031 ZJH 推理样本字典
        CreateDict(&hvSample);  // 20261031 ZJH 新建空字典
        SetDictObject(hoReal, hvSample, HTuple("image"));  // 20261031 ZJH 预处理好的图放进 image 键
        HTuple hvResults;       // 20261031 ZJH 推理结果字典的元组
        ApplyDlModel(m_hvModel, hvSample, HTuple(), &hvResults);  // 20261031 ZJH 推理，输出项取缺省
        // 20261031 ZJH 一个结果都没有：当失败报
        if (hvResults.Length() < 1) {
            // 20261031 ZJH 原因：模型没有结果
            if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "边缘模型没有结果");
            return false;  // 20261031 ZJH 推理失败
        }
        const HTuple hvResult = hvResults[0];  // 20261031 ZJH 只送了一张，取第一个结果
        HObject hoSeg, hoConf;                 // 20261031 ZJH 分割图与置信度图
        GetDictObject(&hoSeg, hvResult, HTuple("segmentation_image"));          // 20261031 ZJH 分割图：每个像素判成边还是背景
        GetDictObject(&hoConf, hvResult, HTuple("segmentation_confidence"));    // 20261031 ZJH 置信度图：每个像素的置信度
        const HRegion hoEdge = HImage(hoSeg).Threshold(1, 255);                 // 20261027 ZJH 判成边的
        const HRegion hoSure = HImage(hoConf).Threshold(dMinConfidence, 1e9);   // 20261027 ZJH 置信的
        *pEdges = hoEdge.Intersection(hoSure).MoveRegion(nRow0, nCol0);        // 20261027 ZJH 回整图坐标
        return true;  // 20261031 ZJH 交回边区域
    } catch (const HException& e) {  // 20261031 ZJH 推理过程出错
        // 20261031 ZJH 原因带上 HALCON 原文与算子名
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "边缘模型推理失败：%1").arg(halconText(e));
        return false;  // 20261031 ZJH 推理失败
    }
}

}   // namespace quartz::tools
