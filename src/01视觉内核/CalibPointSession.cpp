#include "CalibPointSession.h"
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {

// 20260913 ZJH 留一法判离群的门槛：拿掉某个点后总残差要改善到这个倍数以上，才敢说「就是它」。
// 取 3 不取 2：好点之间的随机波动本来就能带来 1.5 倍上下的起伏，2 倍会经常冤枉好点，
// 而冤枉一次的代价是操作员白跑一趟去重采一个本来没问题的位置
constexpr double kOutlierGain = 3.0;

// 20260913 ZJH 覆盖度下界。点挤在画面中央不到一成的地方时，拟合在那一小块内很准，一外插就废——
// 而现场恰恰是拿标定去量画面各处
constexpr double kHullRatioLow = 0.10;

// 20260913 ZJH 二维凸包面积（单调链）。**刻意不用 HALCON 的 shape_trans**：
// 那个要先把坐标取整成像素区域，采点的像素坐标是亚像素的，取整会在点很少、靠得很近时
// 把面积算成 0；这里用浮点鞋带公式，精确且不依赖 HALCON
double convexHullArea(QVector<QPointF> pts) {
    const qsizetype n = pts.size();   // 20260929 ZJH 点数；下标与计数一律用 qsizetype，与 QVector 同型不收窄
    if (n < 3) return 0.0;
    std::sort(pts.begin(), pts.end(), [](const QPointF& a, const QPointF& b) {
        return a.x() != b.x() ? a.x() < b.x() : a.y() < b.y();
    });
    auto cross = [](const QPointF& o, const QPointF& a, const QPointF& b) {
        return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
    };
    QVector<QPointF> hull(2 * n);
    qsizetype k = 0;   // 20260929 ZJH 凸壳当前长度（栈顶位置）
    for (qsizetype i = 0; i < n; ++i) {                       // 下凸壳
        while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0) --k;
        hull[k++] = pts[i];
    }
    for (qsizetype i = n - 2, t = k + 1; i >= 0; --i) {       // 上凸壳
        while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0) --k;
        hull[k++] = pts[i];
    }
    hull.resize(k > 0 ? k - 1 : 0);                     // 首尾重复，去掉一个
    if (hull.size() < 3) return 0.0;
    double dArea = 0.0;                                  // 鞋带公式
    for (qsizetype i = 0, m = hull.size(); i < m; ++i) {   // 20260929 ZJH m = 凸壳顶点数
        const QPointF& a = hull[i];
        const QPointF& b = hull[(i + 1) % m];
        dArea += a.x() * b.y() - b.x() * a.y();
    }
    return std::fabs(dArea) * 0.5;
}

bool pointFinite(const CalibSessionPoint& p) {
    return std::isfinite(p.dRow) && std::isfinite(p.dCol) && std::isfinite(p.dXMm) && std::isfinite(p.dYMm);
}

// 20260913 ZJH 解一组点对并回算 RMS。解不出来（点数不够、共线）返回 false——
// 留一法里这很正常（拿掉一个点就剩 2 个了），不是错误
bool solveRms(const QVector<CalibPointPair>& vec, bool bProjective, double* pRms) {
    CalibTable calib;
    QString strErr;
    if (!calib.setNPoint(vec, bProjective, &strErr)) return false;
    *pRms = calib.residual().dRmsMm;
    return true;
}

}   // namespace

QString calibCoordSourceName(CalibCoordSource src) {
    switch (src) {
        case CalibCoordSource::Manual:   return QCoreApplication::translate("CalibPointSession", "手输");
        case CalibCoordSource::Upstream: return QCoreApplication::translate("CalibPointSession", "上游节点");
        case CalibCoordSource::Comm:     return QCoreApplication::translate("CalibPointSession", "通信读回");
    }
    return QCoreApplication::translate("CalibPointSession", "未知");
}

void CalibPointSession::setImageSize(int nWidth, int nHeight) {
    m_nImageWidth = nWidth > 0 ? nWidth : 0;
    m_nImageHeight = nHeight > 0 ? nHeight : 0;
    m_bDirty = true;
}

void CalibPointSession::setProjective(bool bProjective) {
    if (m_bProjective == bProjective) return;
    m_bProjective = bProjective;
    m_bDirty = true;
}

int CalibPointSession::addPoint(const CalibSessionPoint& pt) {
    // 20260913 ZJH 非有限数当场拒收。放进去的话整个拟合会变 NaN，而现场看到的是「所有点残差都是 NaN」，
    // 完全指不出是哪一个点的问题——正是本类要避免的那种失效
    if (!pointFinite(pt)) return -1;
    m_vecPoints.push_back(pt);
    m_bDirty = true;
    // 20260929 ZJH 规范审查 P1-1：接口的点序号是 int；现场采点以个位到百位计，显式转换不会越界
    return static_cast<int>(m_vecPoints.size()) - 1;
}

bool CalibPointSession::updatePoint(int nIndex, const CalibSessionPoint& pt, QString* pErr) {
    if (nIndex < 0 || nIndex >= m_vecPoints.size()) {
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "点号 %1 超出范围（共 %2 个点）").arg(nIndex).arg(m_vecPoints.size());
        return false;
    }
    if (!pointFinite(pt)) {
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "第 %1 个点含非有限数").arg(nIndex + 1);
        return false;
    }
    // 20260913 ZJH 只改用户能改的那几项，残差与离群标记由 refresh() 说了算，
    // 不让调用方从外面塞进来（那会让界面显示的诊断与实际模型不一致）
    CalibSessionPoint& dst = m_vecPoints[nIndex];
    dst.dRow = pt.dRow; dst.dCol = pt.dCol;
    dst.dXMm = pt.dXMm; dst.dYMm = pt.dYMm;
    dst.pixelSource = pt.pixelSource;
    dst.worldSource = pt.worldSource;
    dst.bEnabled = pt.bEnabled;
    dst.strNote = pt.strNote;
    m_bDirty = true;
    return true;
}

bool CalibPointSession::removePoint(int nIndex, QString* pErr) {
    if (nIndex < 0 || nIndex >= m_vecPoints.size()) {
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "点号 %1 超出范围（共 %2 个点）").arg(nIndex).arg(m_vecPoints.size());
        return false;
    }
    m_vecPoints.remove(nIndex);
    m_bDirty = true;
    return true;
}

bool CalibPointSession::setEnabled(int nIndex, bool bEnabled, QString* pErr) {
    if (nIndex < 0 || nIndex >= m_vecPoints.size()) {
        if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "点号 %1 超出范围（共 %2 个点）").arg(nIndex).arg(m_vecPoints.size());
        return false;
    }
    m_vecPoints[nIndex].bEnabled = bEnabled;
    m_bDirty = true;
    return true;
}

void CalibPointSession::clear() {
    m_vecPoints.clear();
    m_bDirty = true;
}

const QVector<CalibSessionPoint>& CalibPointSession::points() const {
    refresh();
    return m_vecPoints;
}

const CalibSessionStatus& CalibPointSession::status() const {
    refresh();
    return m_status;
}

QVector<CalibPointPair> CalibPointSession::enabledPairs(int nSkipIndex) const {
    QVector<CalibPointPair> vec;
    vec.reserve(m_vecPoints.size());
    for (int i = 0; i < m_vecPoints.size(); ++i) {
        if (i == nSkipIndex || !m_vecPoints[i].bEnabled) continue;
        const CalibSessionPoint& p = m_vecPoints[i];
        CalibPointPair pair;
        pair.dRow = p.dRow; pair.dCol = p.dCol;
        pair.dXMm = p.dXMm; pair.dYMm = p.dYMm;
        vec.push_back(pair);
    }
    return vec;
}

bool CalibPointSession::buildCalibration(CalibTable* pOut, QString* pErr) const {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibPointSession", "内部错误：输出为空"); return false; }
    return pOut->setNPoint(enabledPairs(), m_bProjective, pErr);
}

void CalibPointSession::refresh() const {
    if (!m_bDirty) return;
    m_bDirty = false;
    m_status = CalibSessionStatus();
    for (CalibSessionPoint& p : const_cast<QVector<CalibSessionPoint>&>(m_vecPoints)) {
        p.dResidualMm = 0.0;
        p.bOutlier = false;
    }

    const int nMin = m_bProjective ? 4 : 3;
    QVector<int> vecEnabledIdx;
    for (int i = 0; i < m_vecPoints.size(); ++i) {
        if (m_vecPoints[i].bEnabled) vecEnabledIdx.push_back(i);
    }
    m_status.nEnabled = static_cast<int>(vecEnabledIdx.size());   // 20260929 ZJH 状态字段是 int；点数百级以内
    m_status.nNeeded = std::max(0, nMin - m_status.nEnabled);

    if (m_status.nEnabled < nMin) {
        m_status.strHint = QCoreApplication::translate("CalibPointSession", "%1点标定还差 %2 个点（已采 %3 个，至少要 %4 个）")
                               .arg(m_bProjective ? QCoreApplication::translate("CalibPointSession", "投影") : QCoreApplication::translate("CalibPointSession", "仿射"))
                               .arg(m_status.nNeeded).arg(m_status.nEnabled).arg(nMin);
        return;
    }

    // ---- 整体拟合 ----
    CalibTable calib;
    QString strErr;
    if (!calib.setNPoint(enabledPairs(), m_bProjective, &strErr)) {
        // 20260913 ZJH 点够了却解不出，几乎只有一个原因：共线或全挤在一点上（雅可比退化）。
        // **这一条必须在采点过程中就说**——等人走完九个点再告诉他「这些点排成了一条线」，
        // 他已经白走了一圈
        m_status.bDegenerate = true;
        m_status.strHint = QCoreApplication::translate("CalibPointSession", "这些点解不出标定：%1").arg(strErr);
        m_status.lstAdvice << QCoreApplication::translate("CalibPointSession", "点不能排在一条直线上，也不能挤在同一小块——"
                                             "把平台走成一个铺开的「井」字，覆盖画面四角");
        return;
    }
    m_status.bSolvable = true;
    m_status.dRmsMm = calib.residual().dRmsMm;
    m_status.dMaxMm = calib.residual().dMaxMm;

    // ---- 逐点残差 ----
    double dWorst = -1.0;
    for (int i : vecEnabledIdx) {
        CalibSessionPoint& p = const_cast<CalibSessionPoint&>(m_vecPoints[i]);
        double dX = 0.0, dY = 0.0;
        if (!calib.pixelToWorldMm(p.dRow, p.dCol, &dX, &dY)) continue;
        p.dResidualMm = std::hypot(dX - p.dXMm, dY - p.dYMm);
        if (p.dResidualMm > dWorst) { dWorst = p.dResidualMm; m_status.nWorstIndex = i; }
    }

    // ---- 留一法找离群点 ----
    // 20260913 ZJH **本类的核心**。逐个拿掉重解一次，看总残差改善多少——真正的坏点被拿掉时
    // 改善是断崖式的（实测 4.7e11 倍），好点几乎没有变化。与 Q2 的留出法同一个思路：
    // 不要用参与拟合的数据去评判拟合本身。
    // 实测老实话：单个粗大错误时它与「取残差最大的那个」结论一致；留一法多给的是
    //「排除它能好 N 倍」这个**可执行的量**，以及「排除后确实回到噪声级」这道确认
    //（详见 TestCalibPointSession.cpp 杠杆点那条用例的头注）
    if (m_status.nEnabled > nMin && m_status.dRmsMm > 0.0) {
        double dBestGain = 1.0;
        int nBest = -1;
        for (int i : vecEnabledIdx) {
            double dRmsWithout = 0.0;
            if (!solveRms(enabledPairs(i), m_bProjective, &dRmsWithout)) continue;
            // 20260913 ZJH 分母防零：去掉坏点后残差可能是数值噪声级（合成数据上就是），
            // 直接相除会得到 inf。夹一个下限，让增益变成一个大但有限的数
            const double dGain = m_status.dRmsMm / std::max(dRmsWithout, 1e-12);
            if (dGain > dBestGain) { dBestGain = dGain; nBest = i; }
        }
        if (nBest >= 0 && dBestGain >= kOutlierGain) {
            m_status.nOutlierIndex = nBest;
            m_status.dOutlierGain = dBestGain;
            const_cast<CalibSessionPoint&>(m_vecPoints[nBest]).bOutlier = true;
            const CalibSessionPoint& bad = m_vecPoints[nBest];
            m_status.lstAdvice << QCoreApplication::translate("CalibPointSession", "第 %1 个点很可能采错了（残差 %2 mm，把它排除后总残差能好 %3 倍）："
                                                 "像素来自%4、机械坐标来自%5——先核对机械坐标有没有输错位，再重采这一个点")
                                      .arg(nBest + 1)
                                      .arg(bad.dResidualMm, 0, 'g', 4)
                                      .arg(dBestGain, 0, 'g', 3)
                                      .arg(calibCoordSourceName(bad.pixelSource))
                                      .arg(calibCoordSourceName(bad.worldSource));
        }
    }

    // ---- 覆盖度 ----
    if (m_nImageWidth > 0 && m_nImageHeight > 0) {
        QVector<QPointF> vecPx;
        vecPx.reserve(vecEnabledIdx.size());
        for (int i : vecEnabledIdx) vecPx.push_back(QPointF(m_vecPoints[i].dCol, m_vecPoints[i].dRow));
        m_status.dHullRatio = convexHullArea(vecPx) / (static_cast<double>(m_nImageWidth) * m_nImageHeight);
        if (m_status.dHullRatio < kHullRatioLow) {
            // 20261029 ZJH 全仓审核 A2-16：百分号只写一个——arg / translate 都不处理 %%，原来界面上显示「0.1%%」
            m_status.lstAdvice << QCoreApplication::translate("CalibPointSession", "这些点只盖住画面的 %1%：标定在这一小块内准，"
                                                 "一外插到画面别处就废——把平台走开，覆盖到四角")
                                      .arg(m_status.dHullRatio * 100.0, 0, 'f', 1);
        }
    }

    // 20260913 ZJH 结论里带上残差这个数，现场要抄进记录
    m_status.strHint = m_status.lstAdvice.isEmpty()
        ? QCoreApplication::translate("CalibPointSession", "%1 个点，残差 RMS %2 mm、最大 %3 mm，可以保存")
              .arg(m_status.nEnabled).arg(m_status.dRmsMm, 0, 'g', 4).arg(m_status.dMaxMm, 0, 'g', 4)
        : QCoreApplication::translate("CalibPointSession", "%1 个点，残差 RMS %2 mm、最大 %3 mm；有 %4 条建议待处理")
              .arg(m_status.nEnabled).arg(m_status.dRmsMm, 0, 'g', 4).arg(m_status.dMaxMm, 0, 'g', 4)
              .arg(m_status.lstAdvice.size());
}

}   // namespace quartz::vision
